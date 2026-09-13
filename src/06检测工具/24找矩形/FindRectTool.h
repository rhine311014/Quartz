#pragma once
#include "FindRectParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH M6b 找矩形（A-11）。metrology 骨架与找圆/找椭圆逐句同构，
// 换成 add_metrology_object_rectangle2_measure
class FindRectTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FindRect"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("找矩形"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FindRectParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FindRectParams             m_params;
    HalconCpp::HMetrologyModel m_model;
    bool                       m_bModelReady = false;
    Hlong                      m_nModelWidth = 0, m_nModelHeight = 0;
};
}
