#pragma once
#include "FindCornerAiEdge.h"   // 20261027 ZJH A2-a2a AI 边缘来源
#include "FindCornerParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260913 ZJH M6b 找顶点（A-11）。两条边各拟合一条直线，求交点作为顶点。
// 为什么不用灰度角点检测器（points_foerstner / corner_response），理由写在 FindCornerParams.h 的头注里
class FindCornerTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FindCorner"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("找顶点"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FindCornerParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FindCornerParams           m_params;
    HalconCpp::HMetrologyModel m_model;
    bool                       m_bModelReady = false;
    Hlong                      m_nModelWidth = 0, m_nModelHeight = 0;
    AiEdgeExtractor            m_aiEdge;   // 20261027 ZJH A2-a2a 边缘模型（每个节点实例一份，设备 / 区域尺寸变了才重设）
};
}
