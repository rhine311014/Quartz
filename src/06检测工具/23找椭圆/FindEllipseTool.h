#pragma once
#include "FindEllipseParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH M6b 找椭圆（A-11）。metrology 骨架与找圆逐句同构（模型缓存在算子里、图幅变了才重建、
// 每轮清对象再按基准系变换后的位姿加一个），换的是 add_metrology_object_ellipse_measure
class FindEllipseTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FindEllipse"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("找椭圆"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FindEllipseParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FindEllipseParams          m_params;
    HalconCpp::HMetrologyModel m_model;
    bool                       m_bModelReady = false;
    Hlong                      m_nModelWidth = 0, m_nModelHeight = 0;
};
}
